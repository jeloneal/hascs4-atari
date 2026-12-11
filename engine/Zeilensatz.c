/* Zeilensatz -- wie eine Fensterzeile proportional gesetzt wird
   (siehe Zeilensatz.h) */
#include <string.h>
#include "Charset.h"
#include "Zeilensatz.h"

static int Leer(unsigned c) { return c == 0 || c == ' '; }

/* Woraus Autoren Rahmen, Linien und Schmuck bauen. Kein Punkt (das sind
   Auslassungen oder Fuehrung), kein Ausrufezeichen ("HEUL !!!!"), keine
   Anfuehrungszeichen oder Klammern, die eine Zeile mit Recht vorn und
   hinten traegt. Die griechischen Buchstaben des Atari-Satzes (0xE0 ist
   ein Alpha) sind in den Spielen Schmuck, nie Wort: Allein in Eritra
   zieht mit 56 Alpha eine Wellenlinie. */
static int Rahmenzeichen(unsigned c)
{
	if (c < 0x80) return c && strchr("*#|+=~-_/\\<>^", (int)c) != NULL;
	return c == 0xB0 || c == 0xB7 || (c >= 0x391 && c <= 0x3C9)
	    || (c >= 0x2190 && c <= 0x25FF);
}

typedef struct {
	ZeilenStueck *st;
	unsigned max, zahl;
	int offen;
	int bisFest;          /* das letzte Stueck endet an einem Bild */
	ZeilenStueck jetzt;
	size_t lang;          /* Bytes in jetzt.text */
	unsigned ende;        /* Zelle hinter dem letzten Zeichen */
} Gliederung;

static void Schliessen(Gliederung *g)
{
	if (!g->offen) return;
	while (g->lang > 0 && g->jetzt.text[g->lang - 1] == ' ')
		g->jetzt.text[--g->lang] = '\0';
	g->jetzt.laenge = g->ende - g->jetzt.von;
	g->jetzt.bis = g->jetzt.von + g->jetzt.laenge;
	if (g->zahl > 0 && g->zahl - 1 < g->max && !g->bisFest)
		g->st[g->zahl - 1].bis = g->jetzt.von;
	g->bisFest = 0;
	if (g->zahl < g->max) g->st[g->zahl] = g->jetzt;
	g->zahl++;
	g->offen = 0;
}

static void Anhaengen(Gliederung *g, unsigned c)
{
	char u[8];
	size_t l = Utf8Aus(c, u, sizeof u);
	if (g->lang + l >= ZeilenStueckLaenge) return;
	memcpy(g->jetzt.text + g->lang, u, l);
	g->lang += l;
	g->jetzt.text[g->lang] = '\0';
}

ZeilenArt ZeileGliedern(const unsigned *cp, const unsigned char *umgedreht,
                        unsigned n, ZeilenStueck *st, unsigned max,
                        unsigned *anzahl)
{
	Gliederung g;
	unsigned f, e, i, lauf;
	int fuehrer = 0, davor = 0, bild = 0;
	*anzahl = 0;
	for (f = 0; f < n && Leer(cp[f]); f++) ;
	if (f == n) return ZeileProsa;
	for (e = n - 1; Leer(cp[e]); e--) ;

	/* Ein Bild aus Zeichen. Ein Bindestrich vorn und hinten rahmt kein
	   Bild, sondern eine Zeile ("- Deine Weisheit steigt -"). */
	if (f < e && cp[f] == cp[e] && cp[f] != '-' && Rahmenzeichen(cp[f]))
		return ZeileFest;
	for (i = f, lauf = 0; i <= e; i++) {
		lauf = (i > f && cp[i] == cp[i - 1]) ? lauf + 1 : 1;
		if (lauf >= 4 && Rahmenzeichen(cp[i])) return ZeileFest;
	}

	memset(&g, 0, sizeof g);
	g.st = st; g.max = max;
	i = f;
	while (i <= e) {
		unsigned c = cp[i], k;
		int u = umgedreht ? umgedreht[i] != 0 : 0;
		if (c == ZeilensatzBild) {
			bild = 1;
			Schliessen(&g);
			if (g.zahl > 0 && !g.bisFest) {
				if (g.zahl - 1 < max) st[g.zahl - 1].bis = i;
				g.bisFest = 1;
			}
			i++;
			continue;
		}
		if (Leer(c)) {
			for (k = i; k <= e && Leer(cp[k]); k++) ;
			if (k - i >= 4) Schliessen(&g);
			else if (g.offen) Anhaengen(&g, ' ');
			i = k;
			continue;
		}
		if (c == '.' && davor) {
			unsigned w;
			for (k = i; k <= e && cp[k] == '.'; k++) ;
			for (w = k; w <= e && Leer(cp[w]); w++) ;
			if (k - i >= 8 && w <= e && cp[w] != ZeilensatzBild) {
				Schliessen(&g);
				fuehrer = 1;
				i = k;
				continue;
			}
		}
		if (g.offen && u != g.jetzt.umgedreht) Schliessen(&g);
		if (!g.offen) {
			memset(&g.jetzt, 0, sizeof g.jetzt);
			g.lang = 0;
			g.jetzt.von = i;
			g.jetzt.umgedreht = u;
			g.jetzt.fuehrer = fuehrer;
			fuehrer = 0;
			g.offen = 1;
		}
		Anhaengen(&g, c);
		g.ende = i + 1;
		davor = 1;
		i++;
	}
	Schliessen(&g);
	if (g.zahl > 0 && g.zahl - 1 < max && !g.bisFest) st[g.zahl - 1].bis = n;
	*anzahl = g.zahl < max ? g.zahl : max;

	/* Zentriert: ein Stueck, links und rechts gleich viel Luft -- und
	   mindestens vier Zellen. Zwei oder drei sind ein Rand: Schatten ueber
	   Rhoden rueckt jede Zeile Prosa so ein, und eine fast volle Zeile
	   hat dann rechts zufaellig ebenso viel (gemessen ueber den Korpus,
	   ~/exchange/zeilensatz_korpus.txt). Und nie mit einem Bild in der
	   Zeile: dann ist es eine Beschriftung, keine Ueberschrift -- in der
	   Charaktermaske stand "Magier" so mittig, weil sein Bild zufaellig
	   ebenso weit rechts stand (Rat der Weisen, 2026-10-13). */
	if (g.zahl == 1 && max > 0 && !st[0].fuehrer && !bild) {
		unsigned links = f, rechts = n - 1 - e;
		int d = (int)links - (int)rechts;
		if (links >= 4 && rechts >= 4 && d <= 2 && d >= -2)
			return ZeileMittig;
	}
	return ZeileProsa;
}

/* Endet der Text mit einem Satzzeichen -- auch vor einem schliessenden
   Anfuehrungszeichen oder einer Klammer ("Packt ihn!")? */
static int Satzende(const char *t)
{
	size_t n = strlen(t);
	while (n > 0) {
		unsigned char c = (unsigned char)t[n - 1];
		if (c == '"' || c == '\'' || c == ')' || c == ']') { n--; continue; }
		/* die typografischen Anfuehrungszeichen und Guillemets */
		if (n >= 3 && (unsigned char)t[n - 3] == 0xE2 && (unsigned char)t[n - 2] == 0x80
		 && (c == 0x9C || c == 0x9D || c == 0x98 || c == 0x99)) { n -= 3; continue; }
		if (n >= 2 && (unsigned char)t[n - 2] == 0xC2 && (c == 0xAB || c == 0xBB)) { n -= 2; continue; }
		return c == '.' || c == '!' || c == '?' || c == ':';
	}
	return 0;
}

static int Kleinbuchstabe(const char *t)
{
	unsigned char c = (unsigned char)t[0];
	if (c >= 'a' && c <= 'z') return 1;
	/* ae oe ue ss in UTF-8 */
	return c == 0xC3 && ((unsigned char)t[1] == 0xA4 || (unsigned char)t[1] == 0xB6
	                  || (unsigned char)t[1] == 0xBC || (unsigned char)t[1] == 0x9F);
}

static int Listenpunkt(const char *t)
{
	const char *p = t;
	if ((t[0] == '-' || t[0] == '*') && t[1] == ' ') return 1;
	if ((unsigned char)t[0] == 0xE2 && (unsigned char)t[1] == 0x80
	 && (unsigned char)t[2] == 0xA2) return 1;                    /* Punkt */
	while (*p >= '0' && *p <= '9') p++;
	return p > t && (*p == '.' || *p == ')') && p[1] == ' ';
}

static void Anfuegen(char *ziel, const char *was)
{
	size_t l = strlen(ziel), w = strlen(was);
	if (l + w >= FliessAbsatzLaenge) w = FliessAbsatzLaenge - 1 - l;
	memcpy(ziel + l, was, w);
	ziel[l + w] = '\0';
}

/* Wie viele Laeufe gleicher Zeichen die Zeile a..e hat, wenn sie
   Schmuck ist: ein Lauf aus irgendeinem Zeichen, oder zwei aus Rahmen-
   zeichen und Guillemets. Sonst 0. */
static int Schmuckzeichen(unsigned c)
{
	return Rahmenzeichen(c) || c == 0xAB || c == 0xBB;
}

static int SchmuckLaeufe(const unsigned *z, unsigned a, unsigned e)
{
	unsigned x;
	int laeufe = 1;
	for (x = a + 1; x <= e; x++)
		if (z[x] != z[x - 1]) laeufe++;
	if (laeufe == 1) return Leer(z[a]) ? 0 : 1;
	if (laeufe > 2) return 0;
	for (x = a; x <= e; x++)
		if (!Schmuckzeichen(z[x])) return 0;
	return laeufe;
}

FliessGrundTyp FliessGrund;
unsigned FliessGrundZeile;

const char *FliessGrundName(FliessGrundTyp g)
{
	static const char *const n[FliessGrundZahlEnde] = {
		"keiner", "Bild in einer Zelle", "umgedrehte Zelle", "Zeichenbild",
		"Fuehrungspunkte", "Spalten", "Zahlenspalte", "Stueckzahl",
		"zu lang", "fremde Tinte", "Bild ohne Punkte", "Markierung",
		"zu viele Absaetze" };
	return (unsigned)g < FliessGrundZahlEnde ? n[g] : "?";
}

#define NICHT(g) do { FliessGrund = (g); FliessGrundZeile = y; return -1; } while (0)

static int Absaetze(const unsigned *zellen, const unsigned char *umgedreht,
                    unsigned spanne, unsigned zeilen,
                    const unsigned char *zeilenBreite,
                    const unsigned char *zeilenArt,
                    FliessAbsatz *aus, int max)
{
	int n = 0, offen = 0, leer = 0, blockOffen = 0;
	unsigned y, vorA = 0, vorE = 0, bloecke = 0;
	FliessGrund = FliessGrundKeiner;
	FliessGrundZeile = 0;
	if (spanne == 0 || spanne > 256) { FliessGrund = FliessGrundLang; return -1; }
	for (y = 0; y < zeilen; y++) {
		const unsigned *z = zellen + (size_t)y * spanne;
		const unsigned char *u = umgedreht ? umgedreht + (size_t)y * spanne : NULL;
		unsigned breite = zeilenBreite && zeilenBreite[y] && zeilenBreite[y] <= spanne
		                ? zeilenBreite[y] : spanne;
		int zart = zeilenArt ? zeilenArt[y] : FliessZeileText;
		ZeilenStueck st[8];
		unsigned x, a = breite, e = 0, anzahl = 0, wort = 0;
		ZeilenArt art;
		const char *t;
		FliessGrundTyp block = FliessGrundKeiner;
		/* Ein Bild: ein Absatz fuer sich, alle seine Streifen. */
		if (zart == FliessBildZeile) {
			if (n > 0 && n <= max && aus[n - 1].bild == z[0] && !leer) continue;
			if (leer) {
				if (n < max) { memset(&aus[n], 0, sizeof aus[n]); aus[n].leer = 1; aus[n].quelle = y; }
				n++;
				leer = 0;
			}
			if (n < max) {
				memset(&aus[n], 0, sizeof aus[n]);
				aus[n].bild = z[0];
				aus[n].quelle = y;
			}
			n++;
			offen = 0;
			blockOffen = 0;
			continue;
		}
		/* Eine Antwort, getippt oder angeklickt: ein Absatz fuer sich,
		   so wie sie dasteht. */
		if (zart != FliessZeileText) {
			char u8[8];
			if (leer) {
				if (n < max) { memset(&aus[n], 0, sizeof aus[n]); aus[n].leer = 1; aus[n].quelle = y; }
				n++;
				leer = 0;
			}
			if (n < max) {
				memset(&aus[n], 0, sizeof aus[n]);
				aus[n].antwort = zart;
				aus[n].quelle = y;
				for (x = 0; x < spanne; x++) {
					size_t ul;
					if (!z[x]) break;
					ul = Utf8Aus(z[x], u8, sizeof u8 - 1);
					u8[ul] = '\0';
					Anfuegen(aus[n].text, u8);
				}
				/* ohne die Luecken, die das Raster anhaengt */
				{
					size_t l = strlen(aus[n].text);
					while (l > 0 && aus[n].text[l - 1] == ' ') aus[n].text[--l] = '\0';
				}
			}
			n++;
			offen = 0;
			blockOffen = 0;
			continue;
		}
		for (x = 0; x < breite; x++) {
			if (z[x] == ZeilensatzBild) NICHT(FliessGrundBild);
			if (u && u[x] && !Leer(z[x])) block = FliessGrundUmgedreht;
			if (!Leer(z[x])) { if (a == breite) a = x; e = x; }
		}
		if (a == breite) {            /* eine Leerzeile */
			if (n > 0) leer = 1;
			offen = 0;
			continue;
		}
		if (leer) {
			if (n < max) { memset(&aus[n], 0, sizeof aus[n]); aus[n].leer = 1; aus[n].quelle = y; }
			n++;
			leer = 0;
			offen = 0;
		}
		if (block) goto blockzeile;
		/* Schmuck: eine Zeile aus nur einem Zeichen, ab vier. Sie spannt
		   sich ueber die neue Breite -- als Wort gesetzt war Eritras
		   Wellenlinie breiter als das Fenster --, kurz und mittig bleibt
		   sie, wie sie ist. Ebenso zwei Laeufe von Schmuckzeichen
		   (Eritras Inschrift 1: «««»»»). */
		if (e - a + 1 >= 4 && SchmuckLaeufe(z, a, e) > 0) {
			unsigned links = a, rechts = breite - 1 - e;
			if (n < max) {
				char u8[8];
				memset(&aus[n], 0, sizeof aus[n]);
				aus[n].quelle = y;
				for (x = a; x <= e; x++) {
					size_t ul = Utf8Aus(z[x], u8, sizeof u8 - 1);
					u8[ul] = '\0';
					Anfuegen(aus[n].text, u8);
				}
				aus[n].von = a;
				aus[n].spalten = breite;
				aus[n].linie = links >= 4 && rechts >= 4
				            && (links > rechts ? links - rechts : rechts - links) <= 2
				             ? 2 : 1;
			}
			n++;
			offen = 0;
			blockOffen = 0;
			continue;
		}
		art = ZeileGliedern(z, u, breite, st, 8, &anzahl);
		if (art == ZeileFest) block = FliessGrundFest;
		else if (anzahl == 0 || anzahl > 8) block = FliessGrundStuecke;
		else if (st[0].fuehrer) block = FliessGrundFuehrung;
		if (!block && anzahl > 1) {
			/* Blocksatz: ein Autor fuellt eine Zeile mit Leerzeichen
			   auf, und vier zwischen zwei Woertern sehen fuer
			   ZeileGliedern wie eine Spalte aus (Eritras Inschrift 1,
			   Lew Palm 2026-10-17). Schmale Luecken, keine
			   Fuehrungspunkte, kein Stueck nur aus Ziffern: Prosa,
			   die Stuecke mit einem Leerzeichen dazwischen. Eine
			   echte Spalte steht weiter weg oder ist eine Zahl. */
			unsigned k;
			for (k = 0; k < anzahl; k++) {
				const char *q = st[k].text;
				if (st[k].fuehrer) { block = FliessGrundFuehrung; break; }
				if (k > 0 && st[k].von > st[k - 1].von + st[k - 1].laenge + 5) { block = FliessGrundSpalte; break; }
				while (*q == ' ') q++;
				if (*q >= '0' && *q <= '9') {
					while ((*q >= '0' && *q <= '9') || *q == '.' || *q == ',') q++;
					if (*q == '\0') { block = FliessGrundZahl; break; }
				}
			}
			for (k = 1; !block && k < anzahl; k++) {
				size_t l = strlen(st[0].text);
				if (l + 1 + strlen(st[k].text) >= sizeof st[0].text) { block = FliessGrundLang; break; }
				st[0].text[l] = ' ';
				memcpy(st[0].text + l + 1, st[k].text, strlen(st[k].text) + 1);
			}
		}
		if (block) {
blockzeile:
			/* Eine Zeile eines Blocks: die Zellen, wie sie stehen. */
			if (!blockOffen) bloecke++;
			if (n < max) {
				char u8[8];
				memset(&aus[n], 0, sizeof aus[n]);
				aus[n].quelle = y;
				aus[n].block = bloecke;
				aus[n].von = a;
				aus[n].spalten = breite;
				for (x = a; x <= e; x++) {
					size_t ul = Utf8Aus(Leer(z[x]) ? ' ' : z[x], u8, sizeof u8 - 1);
					u8[ul] = '\0';
					Anfuegen(aus[n].text, u8);
					if (u && u[x] && x - a < 8 * sizeof aus[n].umgedreht)
						aus[n].umgedreht[(x - a) / 8] |= (unsigned char)(1u << ((x - a) % 8));
				}
			}
			n++;
			offen = 0;
			blockOffen = 1;
			continue;
		}
		t = st[0].text;
		for (x = a; x < breite && !Leer(z[x]); x++) wort++;
		if (art == ZeileMittig) {
			if (n < max) {
				memset(&aus[n], 0, sizeof aus[n]);
				aus[n].mittig = 1;
				aus[n].quelle = y;
				Anfuegen(aus[n].text, t);
			}
			n++;
			offen = 0;
			blockOffen = 0;
			continue;
		}
		{
			int eingabe = t[0] && t[strlen(t) - 1] == '_';
			/* Ein voller Absatz nimmt nichts mehr an: ein neuer beginnt,
			   statt dass der Rest still wegfaellt. */
			int platz = n > 0 && n <= max
			         && strlen(aus[n - 1].text) + 1 + strlen(t) < FliessAbsatzLaenge - 1;
			int weiter = offen && a == vorA && !Listenpunkt(t) && !eingabe
			          && platz
			          && (vorE + 1 + wort > breite - 1 || !Satzende(aus[n - 1].text));
			if (weiter) {
				char *p = aus[n - 1].text;
				size_t l = strlen(p);
				/* "Kriegs-" / "geschehen": getrennt, nicht ein
				   Bindestrich-Wort */
				if (l >= 2 && p[l - 1] == '-' && p[l - 2] != ' ' && Kleinbuchstabe(t))
					p[l - 1] = '\0';
				else
					Anfuegen(p, " ");
				Anfuegen(p, t);
			} else {
				if (n < max) {
					memset(&aus[n], 0, sizeof aus[n]);
					aus[n].quelle = y;
					Anfuegen(aus[n].text, t);
				}
				n++;
			}
			offen = !eingabe;
			blockOffen = 0;
			vorA = a;
			vorE = e;
		}
	}
	/* Eine Schmucklinie, die unmittelbar an einem Block steht, ist sein
	   Rand ("*****" ueber und unter "* Ein Kasten *"): ueber die Breite
	   gedehnt fiele der Kasten auseinander. */
	{
		int i, m = n < max ? n : max;
		for (i = 0; i < m; i++) {
			unsigned nb = 0;
			if (!aus[i].linie) continue;
			if (i > 0 && aus[i - 1].block) nb = aus[i - 1].block;
			else if (i + 1 < m && aus[i + 1].block) nb = aus[i + 1].block;
			if (!nb) continue;
			aus[i].linie = 0;
			aus[i].block = nb;
		}
	}
	return n;
}

int FliessAbsaetze(const unsigned *zellen, const unsigned char *umgedreht,
                   unsigned breite, unsigned zeilen, FliessAbsatz *aus, int max)
{
	return Absaetze(zellen, umgedreht, breite, zeilen, NULL, NULL, aus, max);
}

int FliessAbsaetzeZeilen(const unsigned *zellen, unsigned breite, unsigned zeilen,
                         const unsigned char *zeilenBreite,
                         const unsigned char *zeilenArt,
                         FliessAbsatz *aus, int max)
{
	return Absaetze(zellen, NULL, breite, zeilen, zeilenBreite, zeilenArt, aus, max);
}

unsigned SchmuckDehnen(const char *text, unsigned n, char *aus, size_t max)
{
	enum { LaeufeMax = 16 };
	struct { char z[8]; size_t zl; unsigned laenge, neu; } lauf[LaeufeMax];
	unsigned laeufe = 0, gesamt = 0, rest, i, k, zahl = 0;
	size_t l = 0;
	const char *p = text;
	if (max == 0) return 0;
	aus[0] = '\0';
	while (*p) {
		size_t zl;
		(void)Utf8Codepoint(p, &zl);
		if (zl == 0 || zl >= sizeof lauf[0].z) break;
		if (laeufe > 0 && lauf[laeufe - 1].zl == zl
		 && memcmp(lauf[laeufe - 1].z, p, zl) == 0)
			lauf[laeufe - 1].laenge++;
		else {
			if (laeufe == LaeufeMax) break;
			memcpy(lauf[laeufe].z, p, zl);
			lauf[laeufe].zl = zl;
			lauf[laeufe].laenge = 1;
			laeufe++;
		}
		gesamt++;
		p += zl;
	}
	if (laeufe == 0 || n == 0) return 0;
	/* Jeder Lauf eines, solange es reicht; der Rest nach Anteil. */
	rest = n >= laeufe ? n - laeufe : 0;
	for (i = 0, k = 0; i < laeufe; i++) {
		lauf[i].neu = (n >= laeufe ? 1 : (i < n)) +
		              (unsigned)((unsigned long)lauf[i].laenge * rest / gesamt);
		k += lauf[i].neu;
	}
	lauf[0].neu += n - k;
	for (i = 0; i < laeufe; i++)
		for (k = 0; k < lauf[i].neu && l + lauf[i].zl < max; k++) {
			memcpy(aus + l, lauf[i].z, lauf[i].zl);
			l += lauf[i].zl;
			zahl++;
		}
	aus[l] = '\0';
	return zahl;
}
