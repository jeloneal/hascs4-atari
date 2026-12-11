/* Die Spielauswahl vor dem Start (siehe aufgaben/spielwahl.md). */
#include <string.h>
#include "compat.h"
#include "System.h"
#include "Graphics.h"
#include "Output.h"
#include "Global.h"
#include "GameScanner.h"
#include "Spielwahl.h"
#include "Charset.h"

/* Die Liste steht in einem Fenster aus Kacheln des alten Schirms
   (40 x 25): der Rahmen liegt auf den Randkacheln, die Zeilen innen.
   Eine Textzeile ist eine Kachelzeile hoch. */
#define ListeX1 3
#define ListeY1 1
#define ListeX2 36
#define ListeY2 23
#define ListeZeilen (ListeY2 - ListeY1 - 1)   /* sichtbare Listenzeilen */
#define KopfSpalte 10       /* Textzelle der Ueberschrift einer Gruppe */
#define TitelSpalte 12      /* Textzelle des Titels eines Spiels */
#define TitelZeichen 40     /* so viele Zeichen des Titels zeigen */

/* Die Sprachwahl in einem kleinen Fenster. */
#define SprachX1 12
#define SprachY1 9
#define SprachX2 30
#define SprachY2 16
#define SprachZeilen (SprachY2 - SprachY1 - 1)
#define SprachSpalte 28

static const char *const swKopf[] = {
	"", "Die gro\xc3\x9f" "en Abenteuer", "Weitere Abenteuer", "Fundst\xc3\xbc" "cke"
};

#define swListeMax (MAX_GAMES + 4)

/* Eine Zeile der Liste: spiel -1 ist eine Ueberschrift (gruppe ihr Name),
   sonst der Index des Spiels im Katalog. */
typedef struct { int spiel, gruppe; } swZeileTyp;

static swZeileTyp swZeilen[swListeMax];
static int swZahl;                /* Zeilen in der Liste */
static int swKatalog[MAX_GAMES];  /* Spiel k in der Liste: Katalogindex */
static int swListe[MAX_GAMES];    /* Spiel k: seine Zeile in der Liste */
static int swSpiele;              /* Spiele in der Liste */
static int swOben;                /* erste sichtbare Listenzeile */

static int swGruppe(const GameCatalog *k, int i)
{
	int g = k->games[i].gruppe;
	return g >= SpielGruppeGross && g <= SpielGruppeFund ? g : SpielGruppeWeitere;
}
static int swRang(const GameCatalog *k, int i)
{
	return k->games[i].rang > 0 ? k->games[i].rang : 0xFFFF;
}
/* Steht a vor b: kleinerer Rang zuerst, wobei 0 oder weniger hinter
   allen anderen zaehlt; gleicher Rang: der Titel aufsteigend. */
static int swVor(const GameCatalog *k, int a, int b)
{
	int ra = swRang(k, a), rb = swRang(k, b);
	if (ra != rb) return ra < rb;
	return strcmp(k->games[a].title, k->games[b].title) < 0;
}
/* Die Liste fuellen: die Zeilen in ihrer Reihenfolge, je Spiel seine
   Zeile. 1, wenn ueberhaupt Spiele in der Liste stehen. */
static int swOrdnen(const GameCatalog *k)
{
	static int sammel[MAX_GAMES];
	int g, i, z, n;
	swZahl = swSpiele = 0;
	for (g = SpielGruppeGross; g <= SpielGruppeFund; g++) {
		n = 0;
		for (i = 0; i < k->count && i < MAX_GAMES; i++)
			if (!k->games[i].unter[0] && swGruppe(k, i) == g)
				sammel[n++] = i;
		if (!n) continue;
		for (i = 1; i < n; i++) {   /* Einfuegen: bei Gleichem bleibt die Katalogreihenfolge */
			int j = sammel[i];
			for (z = i - 1; z >= 0 && swVor(k, j, sammel[z]); z--)
				sammel[z + 1] = sammel[z];
			sammel[z + 1] = j;
		}
		swZeilen[swZahl].spiel = -1;
		swZeilen[swZahl].gruppe = g;
		swZahl++;
		for (i = 0; i < n; i++) {
			swZeilen[swZahl].spiel = sammel[i];
			swZeilen[swZahl].gruppe = g;
			swListe[swSpiele] = swZahl;
			swKatalog[swSpiele] = sammel[i];
			swSpiele++;
			swZahl++;
		}
	}
	return swSpiele != 0;
}

static void swMarkieren(int m)
{
	FensterMarkieren(ListeX1 + 1, ListeY1 + 1 + swListe[m] - swOben, ListeX2 - 1);
}
/* Das Fenster der Liste von neuem zeichnen: die Zeilen ab swOben,
   das markierte Spiel. */
static void swZeichnen(const GameCatalog *k, int m)
{
	int i;
	ReserveScreen(ListeX1, ListeY1, ListeX2, ListeY2);
	for (i = 0; i < ListeZeilen && swOben + i < swZahl; i++) {
		swZeileTyp *z = &swZeilen[swOben + i];
		char buf[4 * TitelZeichen + 8];
		if (z->spiel < 0)
			PrintAt(KopfSpalte, ListeY1 + 1 + i, (char *)swKopf[z->gruppe]);
		else {
			Utf8CopyChars(buf, sizeof buf, k->games[z->spiel].title, TitelZeichen);
			PrintAt(TitelSpalte, ListeY1 + 1 + i, buf);
		}
	}
	swMarkieren(m);
}
/* Markiert Spiel m und rollt die Liste, wenn es nicht sichtbar ist;
   bleibt das Bild gleich, wird nur die Markierung gesetzt. */
/* Die erste sichtbare Zeile, damit m sichtbar ist und, wenn es das
   erste seiner Gruppe ist, seine Ueberschrift direkt darueber. */
static int swObenFuer(int m)
{
	int zeile = swListe[m], neu = swOben;
	if (zeile < neu) neu = zeile;
	if (zeile > neu + ListeZeilen - 1) neu = zeile - ListeZeilen + 1;
	if (zeile > 0 && swZeilen[zeile - 1].spiel < 0 && neu > zeile - 1)
		neu = zeile - 1;
	if (neu < 0) neu = 0;
	return neu;
}
static void swZeigen(const GameCatalog *k, int m)
{
	int neu = swObenFuer(m);
	if (neu == swOben) {
		swMarkieren(m);
		return;
	}
	swOben = neu;
	swZeichnen(k, m);
}

static void swMarkSprache(int s)
{
	FensterMarkieren(SprachX1 + 1, SprachY1 + 1 + s, SprachX2 - 1);
}
static void swSprachenZeichnen(const GameCatalog *k, int m, int s)
{
	const GameEntry *e = &k->games[swKatalog[m]];
	int i;
	ReserveScreen(SprachX1, SprachY1, SprachX2, SprachY2);
	for (i = 0; i < e->num_languages && i < SprachZeilen; i++)
		PrintAt(SprachSpalte, SprachY1 + 1 + i, e->languages[i].display_name);
	swMarkSprache(s);
}

int SpielwahlZeigen(const GameCatalog *k, int *lang)
{
	unsigned x, y;
	BITSET b;
	char ch;
	int m, stufe, sprache, i;

	*lang = 0;
	if (!swOrdnen(k)) return -1;
	m = 0;
	for (i = 0; i < swSpiele; i++)
		if (k->games[swKatalog[i]].einstieg) { m = i; break; }
	swOben = 0;
	swOben = swObenFuer(m);   /* das markierte Spiel sichtbar, seine Ueberschrift darueber */
	swZeichnen(k, m);
	stufe = 0;
	for (;;) {
		WaitInput(&x, &y, &b, &ch, -1);
		if (!stufe) {
			int neu = m;
			if (ch == 27) break;
			else if (ch == '2') neu++;
			else if (ch == '8') neu--;
			else if (ch == '3') neu += 10;
			else if (ch == '9') neu -= 10;
			else if (ch == '1') neu = swSpiele - 1;
			else if (ch == '7') neu = 0;
			else if ((unsigned char)(ch | 32) >= 'a' && (unsigned char)(ch | 32) <= 'z') {
				for (i = 1; i <= swSpiele; i++) {
					int t = (m + i) % swSpiele;
					if (((unsigned char)k->games[swKatalog[t]].title[0] | 32)
					     == ((unsigned char)ch | 32)) {
						neu = t;
						break;
					}
				}
			}
			else if (ch == 13 || ch == '5') {
				if (k->games[swKatalog[m]].num_languages <= 1) {
					ClearScreenNoGame();
					return swKatalog[m];
				}
				stufe = 1;
				sprache = 0;
				swSprachenZeichnen(k, m, sprache);
				continue;
			}
			else continue;          /* jede andere Taste laesst alles */
			if (neu < 0) neu = 0;
			if (neu > swSpiele - 1) neu = swSpiele - 1;
			if (neu != m) {
				m = neu;
				swZeigen(k, m);
			}
		} else {
			const GameEntry *e = &k->games[swKatalog[m]];
			if (ch == 27) {
				stufe = 0;
				swZeichnen(k, m);   /* zurueck zur Liste, dasselbe Spiel markiert */
			} else if (ch == 13 || ch == '5') {
				*lang = sprache;
				ClearScreenNoGame();
				return swKatalog[m];
			} else if (ch == '2' && sprache < e->num_languages - 1) {
				sprache++;
				swMarkSprache(sprache);
			} else if (ch == '8' && sprache > 0) {
				sprache--;
				swMarkSprache(sprache);
			}
		}
	}
	ClearScreenNoGame();
	return -1;
}
