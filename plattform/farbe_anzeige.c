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

#include "untergrund.inc"
typedef struct FarbEintrag { uint32_t hash; int durch; uint16_t *planar; uint32_t maske[16]; uint16_t *dunkel; const struct FarbEintrag *eigen; unsigned char ug; } FarbEintrag;      /* planar: 16 * ebenen Worte; maske: je Maske wortweise verdoppelt (m * 0x10001), für die 32-Bit-Rechnung in MischZeichnen */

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
static unsigned char Pal16[16][3], Pal256[256][3]; static int Grau = 1, Hell;      /* Farbe unter durchsichtigen Bildern außerhalb von Spielfeld und Fenstern: die dem Dunkelgrau (60,60,60) nächste */
/* Was auf jeder Kachel steht: die 32 Bytes des Schwarzweiß-Bilds zuletzt als 16 Big-Endian-Worte fortlaufend im
   Speicher (Vergleich und Kopie gehen dann über gespeicherten Speicher, nicht über 16 weit zerstreute Zeilen),
   dazu der zuletzt für diese Bytes gefundene Eintrag (e; gueltig, wenn da — derselbe Inhalt ergibt immer denselben
   Eintrag). Inhalt und Eintrag in einem Struct je Kachel, damit das Nachschlagen in denselben Cachezeilen liegt wie
   der Inhalt. Die Art (0 fällig, 1 zweifarbig, 2 Farbbild) steht in einem eigenen Array, das `alles` per memset
   zuruecksetzen kann; der Boden (sein Eintrag und seine Feldnummer) in eigenen Arrays, denn der uebersprungene
   Durchlauf liest nur diese und die Art — alles weitmaschig, ohne die 40 Bytes je Kachel. */
typedef struct { uint16_t b[16]; const FarbEintrag *e; unsigned char da; } KachelStand;
static KachelStand KS[25][40];
static const FarbEintrag KeinBoden;      /* in Boden: durchsichtiges Bild auf einem Feld ohne Farbbild, über Grau. Nicht NULL, sonst bliebe das Grau stehen, wenn der Held weitergeht */
static unsigned char FarbeStufe[25][40];      /* welt.c: StufeNormal, StufeErinnert, StufeUnbekannt */
static unsigned char DunkelFarbe[256]; static int DunkelFarbeDa;      /* Farbnummer -> gedämpfte, bei 256 Farben; gerechnet beim ersten Gebrauch */
static unsigned char Art[25][40]; static const FarbEintrag *Boden[25][40]; static unsigned GrundFeld[25][40];
/* Merkt nachgeschlagene Kacheln (Inhalt -> Eintrag, auch für "nicht gefunden"): dieselben 32 Bytes ergeben immer denselben Eintrag.
   Der Inhalt liegt als 16 Worte vor (jedes die Big-Endian-Wert der beiden Bildbytes), so ist der Vergleich ausgerichtet und wortweise.
   Die Auffüllung macht den Eintrag zu 64 Bytes, damit der Index eine einfache Shift wird; b beginnt auf Byte 32, also an einer
   vierfach geraden Adresse, damit der 68030 die acht Langwort-Vergleiche ausgerichtet lesen kann. */
#define MerkPlatz 1024
static struct { uint32_t summe; const FarbEintrag *e; unsigned char da; unsigned char pad[23]; uint16_t b[16]; } Merk[MerkPlatz];

int FarbeAktiv(void) { return FarbeAn; }
const FarbZiel *FarbeZiel(void) { return &FZ; }
void FarbeSchirm(const FarbZiel *z) { FZ = *z; FarbeAn = 1; memset(Art, 0, sizeof Art); }

static unsigned Be16(const unsigned char *p) { return (unsigned)p[0] << 8 | p[1]; }
static uint32_t Be32(const unsigned char *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

void FarbeFreigeben(void) { unsigned i; for (i = 0; i < TabZahl; i++) free(Tab[i].dunkel); DunkelFarbeDa = 0; memset(FarbeStufe, 0, sizeof FarbeStufe); free(Tab); free(TabPlanar); Tab = NULL; TabPlanar = NULL; TabZahl = 0; memset(Art, 0, sizeof Art); memset(Merk, 0, sizeof Merk); memset(KS, 0, sizeof KS); memset(Boden, 0, sizeof Boden); memset(GrundFeld, 0, sizeof GrundFeld); }

/* FARBE16.DAT (4 Ebenen) bzw. FARBE256.DAT (8 Ebenen) aus dem Ordner des Spiels (werkzeuge/farbe.py): die Bilder liegen dort schon in Ebenen,
   wie im Farbschirm, und werden Eintrag für Eintrag gelesen, ohne Umrechnen. Liefert die Palette (16 oder 256 Farben, je drei Bytes) oder NULL. */
static const FarbEintrag *Suchen(uint32_t h);
/* Die der Farbe r, g, b nächste der Palette */
static int Naechste(const unsigned char *pal, unsigned n, int r, int g, int b)
{
	long best = -1; unsigned i; int f = 0;
	for (i = 0; i < n; i++) { long dr = pal[3 * i] - r, dg = pal[3 * i + 1] - g, db = pal[3 * i + 2] - b, d2 = dr * dr + dg * dg + db * db; if (best < 0 || d2 < best) { best = d2; f = (int)i; } }
	return f;
}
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
	Tab = calloc(n, sizeof *Tab); TabPlanar = malloc((size_t)n * 16 * eb * 2);
	if (!Tab || !TabPlanar) { fclose(f); FarbeFreigeben(); return NULL; }
	for (i = 0; i < n; i++) {
		if (fread(e, 1, groesse, f) != groesse) { fclose(f); FarbeFreigeben(); return NULL; }
		Tab[i].hash = Be32(e); Tab[i].durch = e[4]; Tab[i].planar = TabPlanar + (size_t)i * 16 * eb;
		for (j = 0; j < 16; j++) Tab[i].maske[j] = (uint32_t)Be16(e + 6 + 2 * j) * 0x10001u;
		for (j = 0; j < 16 * eb; j++) Tab[i].planar[j] = (uint16_t)Be16(e + 38 + 2 * j);
	}
	fclose(f);
	TabZahl = n;
	{       /* Objekt-Felder: Art und eigener Boden (untergrund.inc); beide Listen sind nach Hash geordnet */
		unsigned u = 0;
		for (i = 0; i < n; i++) {
			while (u < sizeof UgTabelle / sizeof *UgTabelle && UgTabelle[u].bild < Tab[i].hash) u++;
			if (u == sizeof UgTabelle / sizeof *UgTabelle) break;
			if (UgTabelle[u].bild != Tab[i].hash) continue;
			Tab[i].ug = UgTabelle[u].art; Tab[i].eigen = UgTabelle[u].boden ? Suchen(UgTabelle[u].boden) : NULL;
			if (Tab[i].eigen && Tab[i].eigen->durch) Tab[i].eigen = NULL;
		}
	}
	Grau = Naechste(pal, 1u << eb, 60, 60, 60); Hell = Naechste(pal, 1u << eb, 205, 195, 170);
	return pal;
}

/* Die linke untere Ecke eines Fensterrahmens hat in der Sammlung von HASCS IV ein Farbbild (ein Stück Holz), als einziges Stück des Rahmens.
   HASCS IV zeigt diesen Rahmen in Farbe nicht, bei uns stand dort ein fremdes Symbol: die Ecke bleibt zweifarbig wie der übrige Rahmen. */
#define RahmenEcke 0x32ee875aUL
static const FarbEintrag *Suchen(uint32_t h)
{
	unsigned lo = 0, hi = TabZahl;
	if (h == RahmenEcke) return NULL;
	while (lo < hi) { unsigned m = (lo + hi) / 2; if (Tab[m].hash < h) lo = m + 1; else hi = m; }
	return lo < TabZahl && Tab[lo].hash == h ? &Tab[lo] : NULL;
}

/* Sucht den Eintrag zu 32 Bytes (k = deren 16 Big-Endian-Worte) im Merk und nur, wenn dort nichts
   passt, im crc32-Suchbaum; merkt auch "nicht gefunden" (e == NULL), damit dasselbe Bild nie zweimal
   gesucht wird. Bei Kollision (zwei Inhalte auf einem Platz) werden weitere Plaetze abgetastet
   (Linearsuchen) statt zu verdraengen: bei ~130 verschiedenen Inhalten in 1024 Plaetzen trifft es fast immer. */
static const FarbEintrag * __attribute__((noinline)) MerkSuchen(const uint16_t *k)
{
	unsigned j, i, n; uint32_t summe = 0; int leer = -1;
	{ const Lang *s = (const Lang *)(const void *)k; for (j = 0; j < 8; j++) summe += s[j]; }   /* als 8 Langworte statt 16 Worten summieren — nur ein Merk-Index, der Vollvergleich unten entscheidet */
	i = (summe ^ (summe >> 9)) & (MerkPlatz - 1);
	for (n = 0; n < 24; n++, i = (i + 1) & (MerkPlatz - 1)) {
		if (!Merk[i].da) { if (leer < 0) leer = (int)i; continue; }
		if (Merk[i].summe != summe) continue;
		/* die 16 Worte liegen hintereinander im Speicher: als 8 Langworte vergleichen */
		const Lang *a = (const Lang *)(const void *)Merk[i].b, *b = (const Lang *)(const void *)k;
		if (a[0] == b[0] && a[1] == b[1] && a[2] == b[2] && a[3] == b[3]
		 && a[4] == b[4] && a[5] == b[5] && a[6] == b[6] && a[7] == b[7]) return Merk[i].e;
	}
	{
		unsigned char kb[32]; const FarbEintrag *e; unsigned zi;
		for (j = 0; j < 16; j++) { kb[2 * j] = (unsigned char)(k[j] >> 8); kb[2 * j + 1] = (unsigned char)k[j]; }
		e = Suchen(mz_crc32(0, kb, 32));
		zi = leer >= 0 ? (unsigned)leer : ((summe ^ (summe >> 9)) & (MerkPlatz - 1));
		Merk[zi].summe = summe; Merk[zi].e = e; Merk[zi].da = 1; memcpy(Merk[zi].b, k, 32);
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

/* Zweifarbig wie Zweifarbig4/8, aber aus dem gemerkten Inhalt (16 Big-Endian-Worte, fortlaufend) statt aus dem
   Bild: dieselben Bytes auf dem Schirm, gelesen wird Speicher statt Bildzeilen. */
static void ZweifarbigStand4(unsigned char *p, unsigned psz, const uint16_t *k)
{
	unsigned j;
	for (j = 0; j < 16; j++, p += psz, k++) {
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
		/* das Bildwort und darunter Null — als zwei Langworte (auf dem Atari dieselben Bytes) */
		((Lang *)(void *)p)[0] = (Lang)*k << 16;
		((Lang *)(void *)p)[1] = 0;
#else
		SchirmWort(p, *k);
		SchirmWort(p + 2, 0);
		SchirmWort(p + 4, 0);
		SchirmWort(p + 6, 0);
#endif
	}
}

static void ZweifarbigStand8(unsigned char *p, unsigned psz, const uint16_t *k)
{
	unsigned j;
	for (j = 0; j < 16; j++, p += psz, k++) {
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
		/* das Bildwort und darunter Null — als vier Langworte (auf dem Atari dieselben Bytes) */
		((Lang *)(void *)p)[0] = (Lang)*k << 16;
		((Lang *)(void *)p)[1] = 0; ((Lang *)(void *)p)[2] = 0; ((Lang *)(void *)p)[3] = 0;
#else
		SchirmWort(p, *k);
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
		const uint32_t *om = oben->maske; const uint16_t *op = oben->planar;
		if (unten) {
			const uint16_t *up = unten->planar;
			for (j = 0; j < 16; j++, p += zeile, om++, op += 4, up += 4) {
				uint32_t mm = *om, nm = ~mm;      /* die Maske ist in der Tabelle schon wortweise verdoppelt */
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
				uint32_t mm = *om, nm = ~mm;      /* die Maske ist in der Tabelle schon wortweise verdoppelt */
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
		const uint32_t *om = oben->maske; const uint16_t *op = oben->planar;
		if (unten) {
			const uint16_t *up = unten->planar;
			for (j = 0; j < 16; j++, p += zeile, om++, op += 8, up += 8) {
				uint32_t mm = *om, nm = ~mm;      /* die Maske ist in der Tabelle schon wortweise verdoppelt */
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
				uint32_t mm = *om, nm = ~mm;      /* die Maske ist in der Tabelle schon wortweise verdoppelt */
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
		uint16_t m = (uint16_t)oben->maske[j], nm = (uint16_t)~m;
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

/* Der Farbeintrag des Feldes f. Je Bild einmal am Inhalt nachgesehen (FelderSprite kann mit dem Level wechseln), danach gemerkt. */
static const FarbEintrag *FeldE[MaxSprites]; static unsigned FeldStand[MaxSprites], BildNr = 1;
static const FarbEintrag *FeldEintrag(unsigned f)
{
	uint16_t gb[16] __attribute__((aligned(4))); const uint16_t *g; unsigned j;
	if (f >= MaxSprites) f = 0;
	if (FeldStand[f] == BildNr) return FeldE[f];
	g = FelderSprite[f];
	for (j = 0; j < 16; j++) gb[j] = *g++;
	FeldStand[f] = BildNr;
	return FeldE[f] = MerkSuchen(gb);
}
/* Der Boden unter einem Objekt-Feld mit durchsichtigem Bild (Fackelständer, Truhe, Busch), vereinfacht nach UntergrundVon in SceneRender.c von HASCS IV:
   Was wächst, steht auf seinem eigenen Boden. Was zur Wand gehört, hat die Wand links und rechts oder oben und unten, sonst die häufigste daneben.
   Alles andere steht auf dem eigenen Boden, wenn er daneben liegt, sonst auf dem häufigsten begehbaren Nachbarn (Gleichstand: oben, links, rechts, unten),
   dann auf dem der Nachbarobjekte, zuletzt auf dem eigenen. NULL: kein Objekt der Liste oder kein Boden bekannt. x, y: Sichtkachel 0..22. */
static const signed char Nachbar[4][2] = { { 0, -1 }, { -1, 0 }, { 1, 0 }, { 0, 1 } };
static const FarbEintrag *NachbarBoden(int x, int y, int wand, int weiter)
{
	const FarbEintrag *k[4], *best = NULL; unsigned i, j, z, bz = 0; int nx, ny;
	for (i = 0; i < 4; i++) {
		unsigned f;
		k[i] = NULL; nx = x + Nachbar[i][0]; ny = y + Nachbar[i][1];
		if (nx < 0 || nx > 22 || ny < 0 || ny > 22) continue;
		f = SichtBereich[nx][ny].Feld;
		if (f >= MaxSprites || !(FeldBegehbar & Felder[f].Spezial) != wand || ((FeldWasser | FeldLava) & Felder[f].Spezial)) continue;
		k[i] = FeldEintrag(f);
		if (k[i] && (k[i]->durch || k[i]->ug)) k[i] = NULL;
	}
	if (wand) { if (k[1] && k[1] == k[2]) return k[1]; if (k[0] && k[0] == k[3]) return k[0]; }
	for (i = 0; i < 4; i++) {
		if (!k[i]) continue;
		for (z = j = 0; j < 4; j++) z += k[j] == k[i];
		if (z > bz) { bz = z; best = k[i]; }
	}
	if (!best && weiter) for (i = 0; i < 4 && !best; i++) {
		const FarbEintrag *e;
		nx = x + Nachbar[i][0]; ny = y + Nachbar[i][1];
		if (nx < 0 || nx > 22 || ny < 0 || ny > 22) continue;
		e = FeldEintrag(SichtBereich[nx][ny].Feld);
		if (e && (e->ug & 1) && !(e->ug & 2) == !wand) best = NachbarBoden(nx, ny, wand, 0);
	}
	return best;
}
static const FarbEintrag *ObjektBoden(const FarbEintrag *e, int x, int y)
{
	const FarbEintrag *u; unsigned i;
	if (!(e->ug & 1)) return NULL;
	if (e->ug & 4 && e->eigen) return e->eigen;
	if (!(e->ug & 2) && e->eigen) for (i = 0; i < 4; i++) {
		int nx = x + Nachbar[i][0], ny = y + Nachbar[i][1];
		if (nx >= 0 && nx <= 22 && ny >= 0 && ny <= 22 && FeldEintrag(SichtBereich[nx][ny].Feld) == e->eigen) return e->eigen;
	}
	u = NachbarBoden(x, y, (e->ug & 2) != 0, 1);
	return u ? u : e->eigen;
}
/* Boden der Spielfeldkachel und der Schlüssel dazu für GrundFeld: die Feldnummer, bei durchsichtigem Feldbild mit FeldObjekt (dann hängt der Boden an den
   Nachbarn, und der schnelle Vergleich mit der Feldnummer soll nicht greifen). */
#define FeldObjekt 0x8000u
static const FarbEintrag *GrundVon(unsigned ty, unsigned tx, unsigned *schluessel)
{
	unsigned f = SichtBereich[tx - 1][ty - 1].Feld; const FarbEintrag *u = FeldEintrag(f);
	*schluessel = f;
	if (u && u->durch) { *schluessel = f | FeldObjekt; u = ObjektBoden(u, (int)tx - 1, (int)ty - 1); }
	return u;
}

/* Hat sich der Boden (Feldnummer unter einem durchsichtigen Bild) seit dem letzten Durchgang geaendert?
   1: Boden wie gemerkt, Kachel darf uebersprungen werden; 0: neu zeichnen. Dieselbe Feldnummer wie zuletzt heißt dasselbe Bild
   (FelderSprite ändert sich nur beim Laden eines Spiels, und dann läuft FarbeLaden mit FarbeFreigeben). */
static int __attribute__((noinline)) BodenGleich(unsigned ty, unsigned tx, int spielfeld, int imFenster)
{
	unsigned f, s; const FarbEintrag *u;
	if (!(spielfeld && !imFenster && tx >= 1 && tx <= 23 && ty >= 1 && ty <= 23 && SichtBereich)) return 1;
	f = SichtBereich[tx - 1][ty - 1].Feld;
	if (f == GrundFeld[ty][tx]) return 1;
	u = GrundVon(ty, tx, &s); if (!u) u = &KeinBoden;
	if (u != Boden[ty][tx] || (u != &KeinBoden && (s | GrundFeld[ty][tx]) & FeldObjekt && s != GrundFeld[ty][tx])) return 0;      /* ohne Boden steht auch kein Feldbild darunter */
	GrundFeld[ty][tx] = s;
	return 1;
}

/* Boden unter einer durchsichtigen Kachel nachschlagen (seltener Pfad: kein Gemerktes oder Feldnummer geaendert).
   Eigene Funktion: der eingebaute KachelNeu-Rumpf soll kein 32-Byte-Array und keine Schleife mitschleppen. */
static const FarbEintrag * __attribute__((noinline)) BodenNeu(unsigned ty, unsigned tx)
{
	unsigned s; const FarbEintrag *unten = GrundVon(ty, tx, &s);
	GrundFeld[ty][tx] = s;
	return unten;
}

static void MischZeichnen(unsigned char *p, unsigned zeile, int eb, const FarbEintrag *oben, const FarbEintrag *unten, unsigned grund);
/* Ein Monster oder Gegenstand auf einem Objekt-Feld (der Held im Gebüsch): erst das Feld auf seinem Boden, dann das Bild darüber. */
static void __attribute__((noinline)) UeberObjekt(unsigned char *ps, unsigned eb, const FarbEintrag *e, const FarbEintrag *feld, const FarbEintrag *unten)
{
	unsigned j, p;
	MischZeichnen(ps, FZ.zeile, (int)eb, feld, unten, (unsigned)Grau);
	for (j = 0; j < 16; j++, ps += FZ.zeile) for (p = 0; p < eb; p++) {
		uint16_t m = (uint16_t)e->maske[j], w = (uint16_t)BildWort(ps + 2 * p);
		SchirmWort(ps + 2 * p, (e->planar[j * eb + p] & m) | (w & ~m));
	}
}

/* Zweifarbig für andere Ebenen als 4 und 8 (allgemeine Farbkachel): Bildworte in Byteseton umformen und
   die gemeinsame Zeichenroutine rufen. Eigene Funktion, damit das 32-Byte-Array nicht in den heissen Rumpf kommt. */
static void __attribute__((noinline)) ZweifarbigAndere(unsigned char *ps, unsigned eb, const uint16_t *k)
{
	unsigned char kb[32]; const uint16_t *kj = k; unsigned char *kbi = kb; unsigned j;
	for (j = 0; j < 16; j++) { kbi[0] = (unsigned char)(kj[j] >> 8); kbi[1] = (unsigned char)kj[j]; kbi += 2; }
	ZweifarbigZeichnen(ps, FZ.zeile, (int)eb, kb, 1, 0);
}

void FarbeStufeSetzen(unsigned ty, unsigned tx, int stufe, int neu)
{
	if (neu || FarbeStufe[ty][tx] != stufe) { FarbeStufe[ty][tx] = (unsigned char)stufe; Art[ty][tx] = 0; }
}

/* Die gedämpfte Farbe zu jeder der 256: Helligkeit, fast ohne Farbton, auf gut die Hälfte und leicht
   bläulich (HASCS IV nimmt 96, 96, 120 von 255, das war hier zu dunkel), davon die nächste der Palette. Über 64 Helligkeitsstufen, sonst dauert es am Falcon zu lange. */
static void DunkelRechnen(void)
{
	unsigned char stufe[64]; unsigned s, i;
	for (s = 0; s < 64; s++) {
		int h = (int)s * 4 + 2, g = h * 145 / 255, b = h * 165 / 255; long best = -1;
		for (i = 0; i < 256; i++) {
			int dr = Pal256[i][0] - g, dg = Pal256[i][1] - g, db = Pal256[i][2] - b;
			long d = (long)(dr * dr) * 3 + (long)(dg * dg) * 4 + (long)(db * db) * 2;
			if (best < 0 || d < best) { best = d; stufe[s] = (unsigned char)i; }
		}
	}
	for (i = 0; i < 256; i++) DunkelFarbe[i] = stufe[(77u * Pal256[i][0] + 151u * Pal256[i][1] + 28u * Pal256[i][2]) >> 10];
	DunkelFarbeDa = 1;
}

/* Das gedämpfte Bild in Ebenen, 16 * eb Worte: aus dem Farbbild oder, wenn es keins gibt, aus dem Schwarzweiß-Bild (k).
   256 Farben: jede Farbe durch ihre gedämpfte ersetzt. 16 Farben: jeder zweite Punkt schwarz (Farbe 1), für Zwischentöne fehlen dort die Farben. */
static void DunkelBauen(uint16_t *aus, const FarbEintrag *e, const uint16_t *k, unsigned eb)
{
	unsigned j, p, x;
	if (eb == 8 && !DunkelFarbeDa) DunkelRechnen();
	for (j = 0; j < 16; j++, aus += eb) {
		uint16_t w[8]; unsigned offen = e && e->durch ? (uint16_t)~e->maske[j] : 0;      /* Löcher im Bild: schwarz */
		for (p = 0; p < eb; p++) w[p] = e ? e->planar[j * eb + p] : p ? 0 : k[j];
		w[0] |= (uint16_t)offen; for (p = 1; p < eb; p++) w[p] &= (uint16_t)~offen;
		if (eb == 8) {
			uint16_t z[8] = { 0 };
			for (x = 0; x < 16; x++) {
				unsigned c = 0, bit = 0x8000u >> x;
				for (p = 0; p < 8; p++) if (w[p] & bit) c |= 1u << p;
				c = DunkelFarbe[c];
				for (p = 0; p < 8; p++) if (c >> p & 1) z[p] |= (uint16_t)bit;
			}
			for (p = 0; p < 8; p++) aus[p] = z[p];
		} else {
			uint16_t m = j & 1 ? 0x5555 : 0xAAAA;
			aus[0] = w[0] | m; for (p = 1; p < eb; p++) aus[p] = w[p] & (uint16_t)~m;
		}
	}
}

static void StufeBauen(const FarbEintrag *e, unsigned eb)
{
	uint16_t *neu;
	if (e->dunkel || !(neu = malloc(16 * eb * 2))) return;
	DunkelBauen(neu, e, NULL, eb); ((FarbEintrag *)e)->dunkel = neu;
}
/* Eine erinnerte oder unbekannte Kachel. Das gedämpfte Bild wird einmal gebaut und am Eintrag aufgehoben (256 bzw. 128 Bytes). */
static void __attribute__((noinline)) StufeZeichnen(unsigned char *ps, unsigned eb, int stufe, const FarbEintrag *e, const uint16_t *k, const FarbEintrag *unten)
{
	static uint16_t einmal[16 * 8]; const uint16_t *pl = einmal; unsigned j;
	if (stufe == StufeUnbekannt) {
		for (j = 0; j < 16; j++, ps += FZ.zeile) { memset(ps, 0, 2 * eb); SchirmWort(ps, 0xFFFF); }
		return;
	}
	if (stufe == StufeHell) {
		/* Die Knopfbilder sind schwarz mit Löchern, ihr Grau ist der Grund dahinter: für einen Knopf, der geht, ist er hell. */
		if (!e) { if (eb == 8) ZweifarbigStand8(ps, FZ.zeile, k); else ZweifarbigStand4(ps, FZ.zeile, k); }
		else if (e->durch) MischZeichnen(ps, FZ.zeile, (int)eb, e, NULL, (unsigned)Hell);
		else if (eb == 8) PlanarZeichnen8(ps, FZ.zeile, e->planar); else PlanarZeichnen4(ps, FZ.zeile, e->planar);
		return;
	}
	if (unten) {      /* Objekt auf seinem Boden, beide gedämpft */
		static FarbEintrag o, u;
		StufeBauen(e, eb); StufeBauen(unten, eb);
		if (e->dunkel && unten->dunkel) { o = *e; o.planar = e->dunkel; u.planar = unten->dunkel; MischZeichnen(ps, FZ.zeile, (int)eb, &o, &u, 0); return; }
	}
	if (e && e->dunkel) pl = e->dunkel;
	else {
		uint16_t *neu = e ? malloc(16 * eb * 2) : NULL;
		DunkelBauen(neu ? neu : einmal, e, k, eb);
		if (neu) { ((FarbEintrag *)e)->dunkel = neu; pl = neu; }
	}
	if (eb == 8) PlanarZeichnen8(ps, FZ.zeile, pl); else PlanarZeichnen4(ps, FZ.zeile, pl);
}

/* Der ganze Durchlauf einer Kachel, als Makro: die heisse Schleife in FarbeZeichnen baut ihn ein (der Aufruf
   mit acht Argumenten kostet auf dem 68030 rund 30–40 Anweisungen und wird ~500- bis ~1000-mal pro Bild gebraucht),
   ZeileKompakt ruft fuer seine seltenen nicht ueberspringbaren Kacheln KachelAussen (echter Aufruf) auf.
   Vorbedingungen: t->b enthaelt den Bildinhalt (der Aufrufer hat das Bild einmal gelesen); `gleich` sagt,
   ob er sich seit dem letzten Durchlauf geaendert hat. Vor dem Makronamen gilt: break verlaesst nur den Rumpf. */
#define KachelNeuRumpf(ty_, tx_, ps_, eb_, spielfeld_, imFenster_, bo_, gleich_) do { \
	KachelStand *t_ = &KS[ty_][tx_]; \
	const FarbEintrag *e_ = NULL, *unten_ = NULL, *altBoden_; \
	altBoden_ = Boden[ty_][tx_]; \
	Boden[ty_][tx_] = NULL; \
	if (bo_ && TabZahl) { \
		/* unveraenderte Kachel: gemerkter Eintrag (Inhalt -> Eintrag) direkt verwenden, sonst nachschlagen */ \
		if (gleich_ && t_->da) e_ = t_->e; \
		else { e_ = MerkSuchen(t_->b); t_->e = e_; t_->da = 1; } \
	} \
	else if (!gleich_) t_->da = 0;           /* Inhalt hat sich geaendert: gemerkter Eintrag ist ungueltig */ \
	if (spielfeld_ && !imFenster_ && FarbeStufe[ty_][tx_]) { \
		if (FarbeStufe[ty_][tx_] == StufeErinnert && e_ && e_->durch && (tx_) >= 1 && (tx_) <= 23 && (ty_) >= 1 && (ty_) <= 23 && SichtBereich) { unten_ = BodenNeu(ty_, tx_); Boden[ty_][tx_] = unten_ ? unten_ : &KeinBoden; } \
		StufeZeichnen(ps_, eb_, FarbeStufe[ty_][tx_], e_, t_->b, unten_); Art[ty_][tx_] = 2; break; } \
	if (!e_) { \
		if (eb_ == 4) { ZweifarbigStand4(ps_, FZ.zeile, t_->b); Art[ty_][tx_] = 1; break; } \
		if (eb_ == 8) { ZweifarbigStand8(ps_, FZ.zeile, t_->b); Art[ty_][tx_] = 1; break; } \
		ZweifarbigAndere(ps_, eb_, t_->b); Art[ty_][tx_] = 1; break; \
	} \
	Art[ty_][tx_] = 2; \
	if (!e_->durch) { if (eb_ == 4) PlanarZeichnen4(ps_, FZ.zeile, e_->planar); else if (eb_ == 8) PlanarZeichnen8(ps_, FZ.zeile, e_->planar); else PlanarZeichnen(ps_, FZ.zeile, (int)eb_, e_->planar); break; } \
	if (spielfeld_ && !imFenster_ && (tx_) >= 1 && (tx_) <= 23 && (ty_) >= 1 && (ty_) <= 23 && SichtBereich) { \
		/* gleiche Feldnummer wie zuletzt: Boden wie gemerkt uebernehmen (GrundFeld und Boden werden zusammen gesetzt) */ \
		if (SichtBereich[(tx_) - 1][(ty_) - 1].Feld == GrundFeld[ty_][tx_] && altBoden_) unten_ = altBoden_ == &KeinBoden ? NULL : altBoden_; \
		else unten_ = BodenNeu(ty_, tx_); \
		Boden[ty_][tx_] = unten_ ? unten_ : &KeinBoden; \
		if (GrundFeld[ty_][tx_] & FeldObjekt) { const FarbEintrag *feld_ = FeldEintrag(GrundFeld[ty_][tx_] & ~FeldObjekt); if (feld_ != e_ && unten_) { UeberObjekt(ps_, eb_, e_, feld_, unten_); break; } } \
	} \
	/* außerhalb des Spielfelds bleibt Boden NULL: dort prueft der nächste Durchgang nicht nach */ \
	MischZeichnen(ps_, FZ.zeile, (int)eb_, e_, unten_, imFenster_ ? 0 : Grau); \
} while (0)

static void __attribute__((noinline)) KachelAussen(unsigned ty, unsigned tx, unsigned char *ps,
	unsigned eb, int spielfeld, int imFenster, int bo, int gleich)
{
	KachelNeuRumpf(ty, tx, ps, eb, spielfeld, imFenster, bo, gleich);
}

/* Die Marken der Anzeigeteile (anzeige.h): was seit dem letzten Bild in das Schwarzweiß-Bild geschrieben wurde. */
unsigned char AnzeigeFaellig[25][40];
void AnzeigeAllesFaellig(void) { memset(AnzeigeFaellig, 1, sizeof AnzeigeFaellig); }

/* Eine Zeile ohne Marken und ohne leere Kacheln: das Bild muss nicht gelesen werden, und der Vergleich
   gegen den gemerkten Zustand laeuft in einer kleinen eigenen Funktion (eigener Registerbedarf, statt
   den eingebauten KachelNeu-Rumpf der warmen Schleife mitzuschleppen). */
static void __attribute__((noinline)) ZeileKompakt(const unsigned char *qr, const unsigned char *bor,
	const unsigned char *artp, const FarbEintrag *const *bp, KachelStand *tp, unsigned char *ps,
	unsigned ty, unsigned eb, int spielfeld, const LeinwandTyp *l, unsigned zlb)
{
	unsigned tx;
	/* Der Boden-Vergleich kommt nur mit Spielfeld, Sichtbereich und Zeile 1..23 vor; ty ist fest,
	   also wird daraus ein Zeilen-Boolean, das pro Kachel nur noch mit tx und dem Fenster verglichen wird. */
	int bodenPruefen = spielfeld && SichtBereich != NULL && ty >= 1 && ty <= 23;
	for (tx = 0; tx < 40; tx++, ps += 2 * eb) {
		unsigned art = artp[tx];
		int imFenster = l && tx >= l->ox && tx < l->ox + l->b && ty >= l->oy && ty < l->oy + l->h;
		int bo = imFenster ? l->kachel[(tx - l->ox) * l->h + ty - l->oy].bank >= 0 : bor[tx];
#ifndef __MINT__
		/* Gegenprobe wie in der warmen Schleife: ohne Marke muss der Inhalt unveraendert sein. */
		{
			const unsigned char *qj = qr + tx * 2; const uint16_t *bj = tp[tx].b; unsigned j; int ungl = 0;
			for (j = 0; j < 16; j++) { if (BildWort(qj) != bj[j]) { ungl = 1; break; } qj += zlb; }
			if (ungl) { fprintf(stderr, "farbe_anzeige: Kachel %u,%u geaendert ohne Marke (KachelFaellig fehlt)\n", tx, ty); abort(); }
		}
#endif
		if (art && art == (unsigned)bo + 1) {      /* dieselbe Pruefung wie in der warmen Schleife */
			if (art != 2 || !bp[tx] ||
				(bodenPruefen && !imFenster && tx >= 1 && tx <= 23 &&
				 SichtBereich[tx - 1][ty - 1].Feld == GrundFeld[ty][tx]) ||
				BodenGleich(ty, tx, spielfeld, imFenster)) continue;
		}
		KachelAussen(ty, tx, ps, eb, spielfeld, imFenster, bo, 1);
	}
}

void FarbeZeichnen(const AnzeigeZiel *bild, int alles, int spielfeld)
{
	const LeinwandTyp *l = FensterLeinwand(); unsigned tx, ty, eb = (unsigned)FZ.ebenen;
	const unsigned char *bor;
	unsigned zlb = bild->zeile;
	if (!FarbeAn) return;
	BildNr++;
	if (spielfeld != BoSpielfeld || AnzeigeTitel != BoTitel) BoNeu(spielfeld);
	if (alles) memset(Art, 0, sizeof Art);
	for (ty = 0; ty < 25; ty++) {
		const unsigned char *qr = bild->basis + ty * 16 * zlb; unsigned char *ps = FZ.basis + ty * 16 * FZ.zeile;
		const unsigned char *fae = AnzeigeFaellig[ty];
		bor = BoBits[ty];
		unsigned char *artp = Art[ty]; const FarbEintrag *const *bp = Boden[ty]; KachelStand *tp = KS[ty];
		/* Zeile ohne Marken und ohne leere Kacheln: kein Bildlesen, kompakter Vergleich (siehe ZeileKompakt).
		   40 Byte = 10 Worte; jedes Wort einzeln per memcpy geholt (eine Anweisung mit fester Groesse,
		   kein memcpy-Aufruf), und die Marken pruefen genuegt, bevor ueberhaupt die Art angesehen wird. */
		{
			unsigned j, marken = 0;
			for (j = 0; j < 10; j++) { uint32_t w; memcpy(&w, fae + 4 * j, 4); if (w) { marken = 1; break; } }
			if (!marken) {
				unsigned leer = 0;
				for (j = 0; j < 10; j++) { uint32_t x; memcpy(&x, artp + 4 * j, 4); if ((x - 0x01010101u) & ~x & 0x80808080u) { leer = 1; break; } }
				if (!leer) { ZeileKompakt(qr, bor, artp, bp, tp, ps, ty, eb, spielfeld, l, zlb); continue; }
			}
		}
		for (tx = 0; tx < 40; tx++, ps += 2 * eb) {
			KachelStand *t = tp + tx;
			unsigned art = artp[tx];
			int imFenster = l && tx >= l->ox && tx < l->ox + l->b && ty >= l->oy && ty < l->oy + l->h;
			int bo = imFenster ? l->kachel[(tx - l->ox) * l->h + ty - l->oy].bank >= 0 : bor[tx];
			/* Verglichen wird nur, was ein Teil seit dem letzten Bild beschrieben hat (oder was ohnehin fällig ist);
			   das Übrige steht wie gemerkt. Das Bild wird dabei nur einmal gelesen: die 16 Worte gehen direkt in t->b
			   und werden dort mit dem gemerkten Inhalt verglichen; hat sich etwas geaendert, liegt der neue Inhalt
			   schon in t->b und muss nicht noch einmal aus dem Bild geholt werden. */
			int gleich;
			if (art && !fae[tx]) {
				gleich = 1;
#ifndef __MINT__
				/* Auf dem PC die Gegenprobe: eine geänderte Kachel ohne Marke wäre ein Teil, der in das Bild schreibt, ohne es zu melden. */
				{
					const unsigned char *qj = qr + tx * 2; const uint16_t *bj = t->b; unsigned j; int ungl = 0;
					for (j = 0; j < 16; j++) { if (BildWort(qj) != bj[j]) { ungl = 1; break; } qj += zlb; }
					if (ungl) { fprintf(stderr, "farbe_anzeige: Kachel %u,%u geaendert ohne Marke (KachelFaellig fehlt)\n", tx, ty); abort(); }
				}
#endif
			}
			else {
				const unsigned char *qj = qr + tx * 2; uint16_t *bj = t->b; unsigned j;
				gleich = 1;
				for (j = 0; j < 16; j++) {
					uint16_t w = (uint16_t)BildWort(qj);
					if (w != bj[j]) gleich = 0;
					bj[j] = w;
					qj += zlb;
				}
			}
			if (art && art == (unsigned)bo + 1) {      /* (Art == 2) == (bo != 0) */
				/* durchsichtig auf dem Spielfeld: bei geaendertem Boden voll durchlaufen, sonst ueberspringen.
				   Der haeufigste Fall (Feldnummer unveraendert) wird hier direkt geprueft, damit der Aufruf
				   von BodenGleich nur im seltenen Fall der Bodenanderung uebrig bleibt. */
				if (gleich && (art != 2 || !bp[tx] ||
					(spielfeld && !imFenster && tx >= 1 && tx <= 23 && ty >= 1 && ty <= 23 && SichtBereich &&
					 SichtBereich[tx - 1][ty - 1].Feld == GrundFeld[ty][tx]) ||
					BodenGleich(ty, tx, spielfeld, imFenster))) continue;
			}
			KachelNeuRumpf(ty, tx, ps, eb, spielfeld, imFenster, bo, gleich);
		}
	}
	memset(AnzeigeFaellig, 0, sizeof AnzeigeFaellig);
}
